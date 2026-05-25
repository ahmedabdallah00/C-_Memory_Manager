#include "memory_manager/debug_config.hpp"
#include "memory_manager/debug_heap.hpp"
#include "memory_manager/hybrid_arena.hpp"
#include "memory_manager/memory_pool.hpp"

#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <vector>

namespace {

constexpr int kIterations = 100'000;
constexpr std::size_t kObjectSize = 64;

using Clock = std::chrono::steady_clock;

template <typename Fn>
[[nodiscard]] double measure_ms(Fn&& fn) {
    const auto start = Clock::now();
    fn();
    const auto end = Clock::now();
    return std::chrono::duration<double, std::milli>(end - start).count();
}

void print_header() {
    std::cout << "Hybrid Memory Manager — Allocator Comparison\n";
    std::cout << "============================================\n";
    std::cout << "Iterations: " << kIterations << ", object size: " << kObjectSize << " bytes\n";
    std::cout << "DebugHeap tracking: "
              << (memory_manager::debug_heap_tracking_enabled() ? "ON (headers + guards)"
                                                                : "OFF (Release malloc)")
              << "\n\n";
}

void compare_allocation_speed() {
    std::cout << "1) Allocation + release (full cycle)\n";
    std::cout << std::string(60, '-') << '\n';

    const double malloc_ms = measure_ms([] {
        std::vector<void*> pointers;
        pointers.reserve(kIterations);
        for (int i = 0; i < kIterations; ++i) {
            pointers.push_back(std::malloc(kObjectSize));
        }
        for (void* pointer : pointers) {
            std::free(pointer);
        }
    });

    memory_manager::HybridArena arena{kObjectSize * static_cast<std::size_t>(kIterations) + 4096};
    const double arena_ms = measure_ms([&arena] {
        for (int i = 0; i < kIterations; ++i) {
            [[maybe_unused]] void* pointer = arena.allocate(kObjectSize, 16);
        }
        arena.reset();
    });

    memory_manager::MemoryPool pool{kObjectSize};
    const double pool_ms = measure_ms([&pool] {
        std::vector<void*> pointers;
        pointers.reserve(kIterations);
        for (int i = 0; i < kIterations; ++i) {
            pointers.push_back(pool.allocate(kObjectSize, 16));
        }
        for (void* pointer : pointers) {
            pool.deallocate(pointer, kObjectSize, 16);
        }
    });

    memory_manager::DebugHeap debug_heap{"BenchmarkHeap"};
    const double debug_ms = measure_ms([&debug_heap] {
        std::vector<void*> pointers;
        pointers.reserve(kIterations);
        for (int i = 0; i < kIterations; ++i) {
            pointers.push_back(debug_heap.allocate(kObjectSize, 16));
        }
        for (void* pointer : pointers) {
            debug_heap.deallocate(pointer);
        }
    });

    std::cout << std::fixed << std::setprecision(3);
    std::cout << "| Allocator        | Time (ms) | vs malloc |\n";
    std::cout << "|------------------|-----------|----------|\n";
    std::cout << "| std::malloc/free | " << std::setw(9) << malloc_ms << " | 1.00x    |\n";
    std::cout << "| HybridArena      | " << std::setw(9) << arena_ms << " | "
              << (malloc_ms / arena_ms) << "x    |\n";
    std::cout << "| MemoryPool       | " << std::setw(9) << pool_ms << " | "
              << (malloc_ms / pool_ms) << "x    |\n";
    std::cout << "| DebugHeap        | " << std::setw(9) << debug_ms << " | "
              << (malloc_ms / debug_ms) << "x    |\n";
    std::cout << '\n';
}

void compare_individual_free_speed() {
    std::cout << "2) Individual deallocation only (after " << kIterations << " allocs)\n";
    std::cout << std::string(60, '-') << '\n';

    std::vector<void*> malloc_pointers(kIterations);
    for (int i = 0; i < kIterations; ++i) {
        malloc_pointers[i] = std::malloc(kObjectSize);
    }

    const double malloc_free_ms = measure_ms([&malloc_pointers] {
        for (void* pointer : malloc_pointers) {
            std::free(pointer);
        }
    });

    memory_manager::HybridArena arena{kObjectSize * static_cast<std::size_t>(kIterations) + 4096};
    for (int i = 0; i < kIterations; ++i) {
        [[maybe_unused]] void* pointer = arena.allocate(kObjectSize, 16);
    }
    const double arena_reset_ms = measure_ms([&arena] {
        arena.reset();
    });

    memory_manager::MemoryPool pool{kObjectSize};
    std::vector<void*> pool_pointers(kIterations);
    for (int i = 0; i < kIterations; ++i) {
        pool_pointers[i] = pool.allocate(kObjectSize, 16);
    }
    const double pool_free_ms = measure_ms([&pool, &pool_pointers] {
        for (void* pointer : pool_pointers) {
            pool.deallocate(pointer, kObjectSize, 16);
        }
    });

    memory_manager::DebugHeap debug_heap{"BenchmarkHeap"};
    std::vector<void*> debug_pointers(kIterations);
    for (int i = 0; i < kIterations; ++i) {
        debug_pointers[i] = debug_heap.allocate(kObjectSize, 16);
    }
    const double debug_free_ms = measure_ms([&debug_heap, &debug_pointers] {
        for (void* pointer : debug_pointers) {
            debug_heap.deallocate(pointer);
        }
    });

    std::cout << "| Deallocation     | Time (ms) | vs malloc free |\n";
    std::cout << "|------------------|-----------|----------------|\n";
    std::cout << "| std::free        | " << std::setw(9) << malloc_free_ms << " | 1.00x          |\n";
    std::cout << "| Arena reset()    | " << std::setw(9) << arena_reset_ms << " | "
              << (malloc_free_ms / arena_reset_ms) << "x          |\n";
    std::cout << "| Pool free        | " << std::setw(9) << pool_free_ms << " | "
              << (malloc_free_ms / pool_free_ms) << "x          |\n";
    std::cout << "| DebugHeap free   | " << std::setw(9) << debug_free_ms << " | "
              << (malloc_free_ms / debug_free_ms) << "x          |\n";
    std::cout << '\n';
}

void compare_overhead_and_use_cases() {
    std::cout << "3) Overhead and recommended use\n";
    std::cout << std::string(60, '-') << '\n';

    memory_manager::DebugHeap debug_heap{"OverheadDemo"};
    memory_manager::MemoryPool pool{kObjectSize};

    std::cout << "Per-allocation overhead (approx):\n";
    std::cout << "  malloc:     system dependent\n";
    std::cout << "  HybridArena: alignment padding only\n";
    std::cout << "  MemoryPool:  "
              << pool.internal_waste_per_slice() << " bytes internal (slice "
              << pool.slice_size() << " vs object " << pool.object_size() << ")\n";

#if MEMORY_MANAGER_DEBUG
    std::cout << "  DebugHeap:   " << memory_manager::DebugHeap::k_header_size
              << " byte header + " << memory_manager::DebugHeap::k_guard_size
              << " byte guard = "
              << (memory_manager::DebugHeap::k_header_size + memory_manager::DebugHeap::k_guard_size)
              << " bytes extra per object\n";
#else
    std::cout << "  DebugHeap:   0 bytes extra (Release uses plain malloc)\n";
#endif

    std::cout << "\nWhen to use which allocator:\n";
    std::cout << "  HybridArena  → frame/temp data, reset() each frame\n";
    std::cout << "  MemoryPool   → many same-size objects (bullets, particles)\n";
    std::cout << "  DebugHeap    → development: leaks, overruns, heap stats\n";
    std::cout << "  malloc       → general purpose / third-party libraries\n";

    (void)debug_heap;
}

} // namespace

int main() {
    print_header();
    compare_allocation_speed();
    compare_individual_free_speed();
    compare_overhead_and_use_cases();
    return 0;
}
