cmake_minimum_required(VERSION 3.20)

project(MemoryManager LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MEMORY_MANAGER_ENABLE_ASAN "Build with AddressSanitizer" OFF)
option(MEMORY_MANAGER_FORCE_DEBUG "Force debug heap tracking in all build types" OFF)

if(MEMORY_MANAGER_FORCE_DEBUG)
    add_compile_definitions(MEMORY_MANAGER_DEBUG=1)
endif()

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_definitions(_DEBUG)
endif()

if(MEMORY_MANAGER_ENABLE_ASAN)
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
endif()

add_library(memory_manager
    src/alignment.cpp
    src/arena_resource.cpp
    src/debug_heap.cpp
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

add_executable(virtual_memory_manual
    virtual_memory_manua.cpp
)

target_compile_options(virtual_memory_manual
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

add_executable(allocator_comparison_benchmark
    benchmarks/allocator_comparison_benchmark.cpp
)

target_link_libraries(allocator_comparison_benchmark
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

add_executable(debug_heap_demo
    examples/debug_heap_demo.cpp
)

target_link_libraries(debug_heap_demo
    PRIVATE
        memory_manager
)

add_executable(debug_heap_tests
    tests/debug_heap_tests.cpp
)

target_link_libraries(debug_heap_tests
    PRIVATE
        memory_manager
)

add_test(NAME debug_heap_tests COMMAND debug_heap_tests)

add_executable(allocator_comparison_tests
    tests/allocator_comparison_tests.cpp
)

target_link_libraries(allocator_comparison_tests
    PRIVATE
        memory_manager
)

add_test(NAME allocator_comparison_tests COMMAND allocator_comparison_tests)
